// Copyright (C) Bas Blokzijl - All rights reserved.

// Members of AConvoy that handle deaths, the cargo caches destroyed trucks leave (their own wrecks or a spawned cache),
// releasing units and the end.

#include "Convoy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyDefinition.h"
#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"

namespace ConvoyCargoConstants
{
	// The convoy actor lingers this long after its last cache resolved, so late events still find it.
	constexpr float SelfDestroyDelaySeconds = 2.f;
}

namespace ConvoyCargoHelpers
{
	/**
	 * @brief A truck whose cargo differs from the definition's (a mixed column) pays its whole share in the resource
	 * of its own cargo type, with the same mapping a captured truck uses; other trucks pay the definition's cargo.
	 * @return The cache value of this truck.
	 */
	FConvoyCargoValue GetCacheValueOfTruck(const FConvoyCargoValue& CargoPerTruck, const EConvoyCargoType TruckCargo,
	                                       const EConvoyCargoType DefinitionCargo, const AActor* TruckActor)
	{
		if (TruckCargo == DefinitionCargo)
		{
			return CargoPerTruck;
		}
		const ASurrenderingCargoTruck* SurrenderingTruck = Cast<ASurrenderingCargoTruck>(TruckActor);
		const FSurrenderingTruckPayoutMapping DefaultMapping;
		const FSurrenderingTruckPayoutMapping& Mapping = SurrenderingTruck != nullptr
			                                                 ? SurrenderingTruck->GetPayoutMapping()
			                                                 : DefaultMapping;
		FConvoyCargoValue Value;
		const int32 Total = CargoPerTruck.GetTotal();
		if (Total > 0)
		{
			Value.Resources.Add(Mapping.GetPayoutResource(TruckCargo), Total);
		}
		return Value;
	}

	/** @return Beside the wreck where the truck died (also off the road on a branch), away from the road centre. */
	FVector GetCacheLocationOfTruck(const FConvoyMember& Truck, const FConvoyRoutePolyline& Polyline,
	                                const float CacheSideOffset)
	{
		const float Side = Truck.LateralOffset >= 0.f ? 1.f : -1.f;
		const AActor* Wreck = Truck.Actor.Get();
		if (not IsValid(Wreck))
		{
			// No wreck to stand beside: its last spot along the main road.
			FVector RouteLocation = Polyline.GetOffsetPoint(Truck.RouteDistance,
			                                                Truck.LateralOffset + Side * CacheSideOffset);
			RouteLocation.Z = Truck.Location.Z;
			return RouteLocation;
		}
		return Wreck->GetActorLocation() + Wreck->GetActorRightVector() * (Side * CacheSideOffset);
	}
}

void AConvoy::UpdateDeaths()
{
	bool bAnyDied = false;
	for (FConvoyMember& Member : M_Members)
	{
		const bool bWasActive = Member.State != EConvoyMemberState::Dead and Member.State != EConvoyMemberState::Released
			and Member.State != EConvoyMemberState::Spawning;
		if (bWasActive and not Member.GetIsAlive())
		{
			OnMemberDied(Member.MemberId);
			bAnyDied = true;
		}
	}
	if (bAnyDied and M_Outcome == EConvoyOutcome::None and M_State != EConvoyState::TrucksLost)
	{
		AssignSlots();
		Broadcast(EConvoyEventType::SlotReassigned, nullptr, FString::Printf(TEXT("trucks=%d"), GetAliveTruckCount()));
	}
}

void AConvoy::OnMemberDied(const int32 MemberId)
{
	FConvoyMember* Member = FindMember(MemberId);
	if (Member == nullptr or Member->State == EConvoyMemberState::Dead or Member->State == EConvoyMemberState::Released)
	{
		return;
	}
	Member->State = EConvoyMemberState::Dead;
	if (Member->Tank.IsValid() and Member->DeathHandle.IsValid())
	{
		Member->Tank->OnUnitDies.Remove(Member->DeathHandle);
	}
	Member->DeathHandle.Reset();
	if (Member->Role != EConvoyUnitRole::Truck)
	{
		Broadcast(EConvoyEventType::EscortDestroyed, Member, Member->UnitName);
		return;
	}
	HandleTruckLost(*Member);
}

void AConvoy::HandleTruckLost(FConvoyMember& Member)
{
	Broadcast(EConvoyEventType::TruckDestroyed, &Member,
	          FString::Printf(TEXT("%s trucks_left=%d"), *Member.UnitName, GetAliveTruckCount()));
	// The mark leaves the wreck at once; UpdateMinimapIcon puts it on the new front truck (none after the last one).
	RemoveConvoyIconIfAttachedTo(Member.Actor.Get());
	// The armoured case truck leaves its own sealed cache instead of the cargo cache.
	const ASurrenderingCargoTruck* SurrenderingTruck = Cast<ASurrenderingCargoTruck>(Member.Actor.Get());
	const bool bDropsCargoCache = SurrenderingTruck == nullptr or SurrenderingTruck->GetDropsConvoyCargoCache();
	if (M_Outcome == EConvoyOutcome::None and bDropsCargoCache)
	{
		ScheduleCargoCache(Member);
	}
	if (GetAliveTruckCount() > 0 or M_State == EConvoyState::TrucksLost or M_Outcome != EConvoyOutcome::None)
	{
		return;
	}
	OnLastTruckGone(M_CapturedTruckCount > 0 ? TEXT("every truck destroyed or captured") : TEXT("every truck destroyed"));
}

void AConvoy::OnLastTruckGone(const FString& Reason)
{
	if (M_Outcome != EConvoyOutcome::None)
	{
		return;
	}
	// A spawn or another death callback may still have a truck to account for.
	if (M_Members.ContainsByPredicate([](const FConvoyMember& Member)
	{
		return Member.Role == EConvoyUnitRole::Truck and Member.State != EConvoyMemberState::Dead
			and Member.State != EConvoyMemberState::Released;
	}))
	{
		return;
	}
	M_Outcome = GetFinalOutcomeWithoutTrucks();
	EndStop(EConvoyStopEndReason::Cancelled, GetNow());
	// The last truck is gone: the escorts stop keeping station and are no longer slowed.
	for (FConvoyMember& Escort : M_Members)
	{
		if (not Escort.GetIsAlive())
		{
			continue;
		}
		if (Escort.Tank.IsValid())
		{
			Escort.Tank->ClearMobilityRestriction(this);
			Escort.AppliedSpeedFraction = 1.f;
		}
		if (Escort.Squad.IsValid())
		{
			Escort.Squad->SetMarchSpeedOverride(0.f);
			Escort.AppliedMarchSpeed = 0.f;
		}
		Escort.bHasOrder = false;
	}
	SetState(EConvoyState::TrucksLost, Reason);
	BroadcastFinishedOutcome();
}

EConvoyOutcome AConvoy::GetOutcomeWithoutTrucks() const
{
	return M_CapturedTruckCount > 0 ? EConvoyOutcome::TrucksStopped : EConvoyOutcome::TrucksDestroyed;
}

bool AConvoy::ReleaseCapturedTruck(AActor* Truck)
{
	if (M_Outcome != EConvoyOutcome::None or not IsValid(Truck))
	{
		return false;
	}
	FConvoyMember* Member = M_Members.FindByPredicate([Truck](const FConvoyMember& Candidate)
	{
		return Candidate.Actor.Get() == Truck;
	});
	if (Member == nullptr or Member->Role != EConvoyUnitRole::Truck or not Member->GetIsAlive())
	{
		return false;
	}
	// Leaves alive: restriction and death binding cleared, so a later death is not a lost convoy truck.
	ReleaseMember(*Member, false);
	++M_CapturedTruckCount;
	if (M_LastThreatTime < 0.0)
	{
		// Escorts left without trucks guard the last threat; a capture without a fight leaves them this spot.
		M_LastThreatLocation = Member->Location;
	}
	RemoveConvoyIconIfAttachedTo(Truck);
	Broadcast(EConvoyEventType::TruckCaptured, Member,
	          FString::Printf(TEXT("%s trucks_left=%d captured=%d"), *Member->UnitName, GetAliveTruckCount(),
	                          M_CapturedTruckCount));
	OnTruckCaptured.Broadcast(this, Truck);
	if (M_Outcome == EConvoyOutcome::None and M_State != EConvoyState::TrucksLost)
	{
		if (GetAliveTruckCount() > 0)
		{
			AssignSlots();
			Broadcast(EConvoyEventType::SlotReassigned, nullptr, FString::Printf(TEXT("trucks=%d"), GetAliveTruckCount()));
		}
		else
		{
			OnLastTruckGone(TEXT("every truck destroyed or captured"));
		}
	}
	return true;
}

void AConvoy::RemoveBranchMinimapIcon()
{
	if (M_BranchIconId == NAME_None)
	{
		return;
	}
	URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, M_BranchIconId);
	M_BranchIconId = NAME_None;
	M_BranchIconActor.Reset();
}

void AConvoy::RemoveConvoyIconIfAttachedTo(const AActor* Actor)
{
	if (M_BranchIconActor.Get() == Actor)
	{
		RemoveBranchMinimapIcon();
	}
	if (M_ConvoyIconId == NAME_None or M_IconActor.Get() != Actor)
	{
		return;
	}
	// The mark follows the front truck of the column; UpdateMinimapIcon puts it on the next one.
	URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, M_ConvoyIconId);
	M_ConvoyIconId = NAME_None;
	M_IconActor.Reset();
}

void AConvoy::ScheduleCargoCache(const FConvoyMember& Truck)
{
	FConvoyCargoCache& Cache = M_Caches.AddDefaulted_GetRef();
	Cache.CacheId = M_NextCacheId++;
	Cache.TruckMemberId = Truck.MemberId;
	Cache.Value = ConvoyCargoHelpers::GetCacheValueOfTruck(M_CargoPerTruck, Truck.CargoType,
	                                                         M_Definition->Cargo.CargoType, Truck.Actor.Get());
	if (int32* Radixite = Cache.Value.Resources.Find(ERTSResourceType::Resource_Radixite))
	{
		*Radixite = M_Definition->GetRadixitePayout(*Radixite);
	}
	Cache.Location = ConvoyCargoHelpers::GetCacheLocationOfTruck(Truck, M_Polyline,
	                                                               M_Definition->Cargo.CacheSideOffset);
	UConvoyRouteLibrary::ProjectToVehicleNavmesh(GetWorld(), Cache.Location, Cache.Location);
	const int32 CacheId = Cache.CacheId;
	TWeakObjectPtr<AConvoy> WeakThis(this);
	FTimerHandle SpawnTimer;
	GetWorld()->GetTimerManager().SetTimer(SpawnTimer, [WeakThis, CacheId]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->SpawnCargoCache(CacheId);
		}
	}, FMath::Max(KINDA_SMALL_NUMBER, M_Definition->Cargo.CacheSpawnDelaySeconds), false);
}

void AConvoy::SpawnCargoCache(const int32 CacheId)
{
	FConvoyCargoCache* Cache = FindCache(CacheId);
	if (not GetIsValidDefinition() or Cache == nullptr)
	{
		return;
	}
	if (not M_Definition->Cargo.bLootOnTruckWreck)
	{
		SpawnCacheFromClass(CacheId);
		return;
	}
	if (TryAdoptTruckWreck(*Cache))
	{
		return;
	}
	const FConvoyMember* Truck = FindMember(Cache->TruckMemberId);
	if (Truck == nullptr or Truck->bHasWreckSpawned)
	{
		// The wreck came and is already gone (scavenged or shot apart): the cargo lands beside the spot instead.
		SpawnCacheFromClass(CacheId);
		return;
	}
	Cache->bWaitingForWreck = true;
	GetWorld()->GetTimerManager().SetTimer(
		Cache->WreckWaitTimer, FTimerDelegate::CreateUObject(this, &AConvoy::OnWreckWaitTimedOut, CacheId),
		FMath::Max(KINDA_SMALL_NUMBER, M_Definition->Cargo.WreckWaitSeconds), false);
}

void AConvoy::OnTruckWreckSpawned(const int32 MemberId, AActor* SpawnedActor)
{
	AScavengeableObject* Wreck = Cast<AScavengeableObject>(SpawnedActor);
	FConvoyMember* Truck = FindMember(MemberId);
	// Other spawned debris is no wreck to carry cargo; only the first scavengeable one counts.
	if (Wreck == nullptr or Truck == nullptr or Truck->bHasWreckSpawned)
	{
		return;
	}
	Truck->Wreck = Wreck;
	Truck->bHasWreckSpawned = true;
	TArray<int32> WaitingCacheIds;
	for (const FConvoyCargoCache& Cache : M_Caches)
	{
		if (Cache.TruckMemberId == MemberId and Cache.bWaitingForWreck)
		{
			WaitingCacheIds.Add(Cache.CacheId);
		}
	}
	// Adopting broadcasts convoy events; look each cache up again instead of holding references across them.
	for (const int32 CacheId : WaitingCacheIds)
	{
		if (FConvoyCargoCache* Cache = FindCache(CacheId))
		{
			TryAdoptTruckWreck(*Cache);
		}
	}
}

bool AConvoy::TryAdoptTruckWreck(FConvoyCargoCache& Cache)
{
	if (not GetIsValidDefinition())
	{
		return false;
	}
	const FConvoyMember* Truck = FindMember(Cache.TruckMemberId);
	AScavengeableObject* Wreck = Truck != nullptr ? Truck->Wreck.Get() : nullptr;
	if (not IsValid(Wreck) or Wreck->IsActorBeingDestroyed())
	{
		return false;
	}
	Cache.bWaitingForWreck = false;
	GetWorld()->GetTimerManager().ClearTimer(Cache.WreckWaitTimer);
	Cache.bIsTruckWreck = true;
	Cache.Location = Wreck->GetActorLocation();
	Wreck->SetIsScavengeEnabled(true);
	RegisterCacheActor(Cache, *Wreck);
	return true;
}

void AConvoy::OnWreckWaitTimedOut(const int32 CacheId)
{
	FConvoyCargoCache* Cache = FindCache(CacheId);
	if (Cache == nullptr or not Cache->bWaitingForWreck)
	{
		return;
	}
	Cache->bWaitingForWreck = false;
	SpawnCacheFromClass(CacheId);
}

void AConvoy::SpawnCacheFromClass(const int32 CacheId)
{
	// A client spawns no cargo cache of its own.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not GetIsValidDefinition() or FindCache(CacheId) == nullptr)
	{
		return;
	}
	TWeakObjectPtr<AConvoy> WeakThis(this);
	const FSoftObjectPath ClassPath = M_Definition->Cargo.CacheClass.ToSoftObjectPath();
	UAssetManager::GetStreamableManager().RequestAsyncLoad(ClassPath, [WeakThis, CacheId, ClassPath]()
	{
		AConvoy* Convoy = WeakThis.Get();
		FConvoyCargoCache* Cache = IsValid(Convoy) ? Convoy->FindCache(CacheId) : nullptr;
		UClass* CacheClass = Cast<UClass>(ClassPath.ResolveObject());
		if (Cache == nullptr or not Convoy->GetIsValidDefinition())
		{
			return;
		}
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		AScavengeableObject* Spawned = IsValid(CacheClass)
			                               ? Convoy->GetWorld()->SpawnActor<AScavengeableObject>(
				                               CacheClass, Cache->Location, FRotator::ZeroRotator, Parameters)
			                               : nullptr;
		if (not IsValid(Spawned))
		{
			Cache->bSpawnFailed = true;
			Convoy->Broadcast(EConvoyEventType::CargoSpawned, nullptr,
			                  FString::Printf(TEXT("cache=%d FAILED class=%s"), CacheId, *ClassPath.ToString()),
			                  Cache->Location);
			Convoy->TryDestroySelfWhenCachesResolved();
			return;
		}
		Convoy->RegisterCacheActor(*Cache, *Spawned);
	});
}

void AConvoy::RegisterCacheActor(FConvoyCargoCache& Cache, AScavengeableObject& CacheActor)
{
	const int32 CacheId = Cache.CacheId;
	CacheActor.SetFixedScavengeRewards(Cache.Value.Resources, M_Definition->Cargo.CacheScavengeSeconds);
	CacheActor.OnScavenged.AddUObject(this, &AConvoy::OnCacheScavenged, CacheId);
	CacheActor.OnScavengedOrDestroyed.AddUObject(this, &AConvoy::OnCacheScavengedOrDestroyed, CacheId);
	Cache.Cache = &CacheActor;
	Cache.SpawnTime = GetNow();
	GetWorld()->GetTimerManager().SetTimer(
		Cache.ExpiryTimer, FTimerDelegate::CreateUObject(this, &AConvoy::OnCacheExpired, CacheId),
		M_Definition->Cargo.CacheLifetimeSeconds, false);
	if (M_Params.bShowOnMinimap)
	{
		Cache.IconId = URTSBlueprintFunctionLibrary::BP_AddCustomMiniMapIconAttachedToActor(
			this, FName(*FString::Printf(TEXT("ConvoyCache_%d_%d"), M_ConvoyId, CacheId)),
			M_Definition->CacheMinimapIcon, Cache.Location, &CacheActor, FRotator::ZeroRotator, true,
			FMinimapIconTextPayload());
	}
	FString Rewards;
	for (const TPair<ERTSResourceType, int32>& Pair : Cache.Value.Resources)
	{
		Rewards += FString::Printf(TEXT("%s:%d "), *Global_GetResourceTypeAsString(Pair.Key), Pair.Value);
	}
	const FVector CacheLocation = Cache.Location;
	Broadcast(EConvoyEventType::CargoSpawned, nullptr,
	          FString::Printf(TEXT("cache=%d actor=%s truck_wreck=%d %s"), CacheId, *CacheActor.GetName(),
	                          Cache.bIsTruckWreck ? 1 : 0, *Rewards), CacheLocation);
}

void AConvoy::OnCacheScavenged(const int32 CacheId)
{
	if (FConvoyCargoCache* Cache = FindCache(CacheId))
	{
		Cache->bScavengeCompleted = true;
	}
}

void AConvoy::OnCacheScavengedOrDestroyed(const int32 CacheId)
{
	// The scavenge object announces "gone" before "scavenged" in the same frame; decide on the next tick.
	TWeakObjectPtr<AConvoy> WeakThis(this);
	GetWorld()->GetTimerManager().SetTimerForNextTick([WeakThis, CacheId]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->ResolveCache(CacheId);
		}
	});
}

void AConvoy::ResolveCache(const int32 CacheId)
{
	FConvoyCargoCache* Cache = FindCache(CacheId);
	if (Cache == nullptr or Cache->bExpired or Cache->bScavenged)
	{
		return;
	}
	if (Cache->bIsTruckWreck and not Cache->bScavengeCompleted)
	{
		ReplaceDestroyedTruckWreckCache(*Cache);
		return;
	}
	Cache->bScavenged = true;
	GetWorld()->GetTimerManager().ClearTimer(Cache->ExpiryTimer);
	if (Cache->IconId != NAME_None)
	{
		URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, Cache->IconId);
		Cache->IconId = NAME_None;
	}
	// Only a finished scavenge pays (the scavenge object paid the player); a cache shot to pieces pays nothing.
	Broadcast(EConvoyEventType::CargoScavenged, nullptr,
	          FString::Printf(TEXT("cache=%d total=%d scavenged=%d"), CacheId,
	                          Cache->bScavengeCompleted ? Cache->Value.GetTotal() : 0,
	                          Cache->bScavengeCompleted ? 1 : 0), Cache->Location);
	TryDestroySelfWhenCachesResolved();
}

void AConvoy::ReplaceDestroyedTruckWreckCache(FConvoyCargoCache& Cache)
{
	// The wreck was shot apart in the fight it died in; the cargo it held lands beside the spot instead of vanishing.
	GetWorld()->GetTimerManager().ClearTimer(Cache.ExpiryTimer);
	if (Cache.IconId != NAME_None)
	{
		URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, Cache.IconId);
		Cache.IconId = NAME_None;
	}
	Cache.bIsTruckWreck = false;
	Cache.Cache.Reset();
	Broadcast(EConvoyEventType::CargoSpawned, nullptr,
	          FString::Printf(TEXT("cache=%d truck wreck destroyed, cache class replaces it"), Cache.CacheId),
	          Cache.Location);
	SpawnCacheFromClass(Cache.CacheId);
}

void AConvoy::OnCacheExpired(const int32 CacheId)
{
	FConvoyCargoCache* Cache = FindCache(CacheId);
	if (Cache == nullptr or Cache->bScavenged or Cache->bExpired)
	{
		return;
	}
	Cache->bExpired = true;
	if (Cache->IconId != NAME_None)
	{
		URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, Cache->IconId);
		Cache->IconId = NAME_None;
	}
	if (Cache->Cache.IsValid())
	{
		Cache->Cache->OnScavengedOrDestroyed.RemoveAll(this);
		Cache->Cache->OnScavenged.RemoveAll(this);
		if (Cache->bIsTruckWreck)
		{
			// The wreck stays where it burns; only its cargo is gone.
			Cache->Cache->SetIsScavengeEnabled(false);
		}
		else
		{
			Cache->Cache->Destroy();
		}
	}
	Broadcast(EConvoyEventType::CargoExpired, nullptr, FString::Printf(TEXT("cache=%d"), CacheId), Cache->Location);
	TryDestroySelfWhenCachesResolved();
}

void AConvoy::ReleaseMember(FConvoyMember& Member, const bool bDespawn)
{
	if (Member.State == EConvoyMemberState::Released or Member.State == EConvoyMemberState::Dead)
	{
		return;
	}
	if (Member.Tank.IsValid())
	{
		if (Member.DeathHandle.IsValid())
		{
			Member.Tank->OnUnitDies.Remove(Member.DeathHandle);
		}
		Member.Tank->ClearMobilityRestriction(this);
	}
	Member.DeathHandle.Reset();
	if (Member.Squad.IsValid())
	{
		Member.Squad->SetMarchSpeedOverride(0.f);
	}
	Member.State = EConvoyMemberState::Released;
	Broadcast(EConvoyEventType::RestrictionCleared, &Member, bDespawn ? TEXT("despawn") : TEXT("released alive"));
	if (not bDespawn)
	{
		return;
	}
	if (Member.Squad.IsValid())
	{
		for (ASquadUnit* Soldier : Member.Squad->GetSquadUnitsChecked())
		{
			if (IsValid(Soldier))
			{
				Soldier->Destroy();
			}
		}
	}
	if (Member.Actor.IsValid())
	{
		Member.Actor->Destroy();
	}
	Broadcast(EConvoyEventType::Despawned, &Member, Member.UnitName);
}

void AConvoy::FinishConvoy(const EConvoyOutcome Outcome, const bool bDespawnUnits)
{
	if (M_Outcome != EConvoyOutcome::None)
	{
		return;
	}
	M_Outcome = Outcome;
	GetWorld()->GetTimerManager().ClearTimer(M_TickTimer);
	for (FConvoyMember& Member : M_Members)
	{
		if (Member.State == EConvoyMemberState::Spawning and Member.Actor.IsValid())
		{
			Member.Actor->Destroy();
			Member.State = EConvoyMemberState::Dead;
			continue;
		}
		if (Member.GetIsAlive())
		{
			ReleaseMember(Member, bDespawnUnits);
		}
	}
	if (M_ConvoyIconId != NAME_None)
	{
		URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, M_ConvoyIconId);
		M_ConvoyIconId = NAME_None;
	}
	RemoveBranchMinimapIcon();
	SetState(EConvoyState::Finished, ConvoyNames::GetOutcomeName(Outcome));
	BroadcastFinishedOutcome();
	TryDestroySelfWhenCachesResolved();
}

void AConvoy::BroadcastFinishedOutcome()
{
	Broadcast(EConvoyEventType::Finished, nullptr,
	          FString::Printf(TEXT("outcome=%s open_caches=%d"), *ConvoyNames::GetOutcomeName(M_Outcome),
	                          GetOpenCacheCount()));
	OnConvoyFinished.Broadcast(this, M_Outcome);
}

void AConvoy::TryDestroySelfWhenCachesResolved()
{
	if (M_State != EConvoyState::Finished)
	{
		return;
	}
	for (const FConvoyCargoCache& Cache : M_Caches)
	{
		const bool bPendingSpawn = not Cache.Cache.IsValid() and not Cache.bSpawnFailed and not Cache.bExpired
			and not Cache.bScavenged;
		if (bPendingSpawn or (not Cache.bScavenged and not Cache.bExpired and not Cache.bSpawnFailed))
		{
			return;
		}
	}
	TWeakObjectPtr<AConvoy> WeakThis(this);
	GetWorld()->GetTimerManager().SetTimer(M_SelfDestroyTimer, [WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->Destroy();
		}
	}, ConvoyCargoConstants::SelfDestroyDelaySeconds, false);
}

void AConvoy::RemoveAllMinimapIcons()
{
	RemoveBranchMinimapIcon();
	if (M_ConvoyIconId != NAME_None)
	{
		URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, M_ConvoyIconId);
		M_ConvoyIconId = NAME_None;
	}
	for (FConvoyCargoCache& Cache : M_Caches)
	{
		if (Cache.IconId != NAME_None)
		{
			URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, Cache.IconId);
			Cache.IconId = NAME_None;
		}
	}
}
