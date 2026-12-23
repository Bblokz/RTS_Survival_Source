// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"

#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "Engine/GameInstance.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/SplineComponent.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/Seeding/RTSSeededMapRoll.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActorHealth/DestructableActorHealth.h"
#include "RTS_Survival/Environment/Splines/DestructibleSpline/DestructibleSplineActor.h"
#include "RTS_Survival/Environment/Splines/RTSActorSplineSystem/RTSActorSpline.h"
#include "RTS_Survival/Procedural/RTSActorProxy/RTSActorProxy.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"

namespace RTSNetMapPrivate
{
	FString Key(const AActor& Actor)
	{
		return UWorld::RemovePIEPrefix(Actor.GetLevel()->GetOutermost()->GetName()) + TEXT(":") + Actor.GetName();
	}

	bool Ice(AActor& Actor)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(&Actor);
		for (UStaticMeshComponent* const Mesh : Meshes)
		{
			UMaterialInterface* const Material = Mesh->GetMaterial(0);
			float Size = 0;
			UTexture* Mask = nullptr;
			FLinearColor Origin;
			if (IsValid(Material) && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("LakeSize"))), Size)
				&& Size > 0 && Material->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(TEXT("StateMask"))), Mask)
				&& Mask && Material->GetVectorParameterValue(FHashedMaterialParameterInfo(FName(TEXT("LakeOrigin"))), Origin))
			{
				return true;
			}
		}
		return false;
	}

	bool Included(AActor& Actor)
	{
		return Actor.IsA<ADestructableEnvActor>() || Actor.IsA<AApartmentDestructibleActor>()
			|| Actor.IsA<ADestructibleSplineActor>() || Actor.IsA<AHPActorObjectsMaster>()
			|| Actor.IsA<ASupplyPoint>() || Actor.IsA<AItemsMaster>() || Actor.IsA<ASquadController>() || Actor.IsA<ATeamWeapon>()
			|| Actor.IsA<ACaptureActor>() || Actor.IsA<AScavengeableObject>() || Ice(Actor);
	}
}

FRTSNetMapIds* FRTSNetMapIds::Get(const UWorld* World)
{
	auto* const Game = World ? World->GetGameInstance() : nullptr;
	auto* const Boot = Game ? Game->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	return Boot && Boot->MapIds.M_World == FObjectKey(World) ? &Boot->MapIds : nullptr;
}

uint32 FRTSNetMapIds::Find(const AActor& Actor)
{
	const auto* const Table = Get(Actor.GetWorld());
	return Table && Table->bEventsActive && not Table->bRejected ? Table->M_Ids.FindRef(FObjectKey(&Actor)) : 0;
}

void FRTSNetMapIds::PollDamagedProp(const AActor& Actor)
{
	if (not Actor.IsA<ADestructableActorHealth>())
	{
		return;
	}
	auto* const Table = Get(Actor.GetWorld());
	if (const uint32 Id = Find(Actor))
	{
		Table->PollIds.AddUnique(Id);
	}
}

AActor* FRTSNetMapIds::Resolve(UWorld& World, const uint32 Id)
{
	const auto* const Table = Get(&World);
	return Table && Table->bEventsActive && Table->bVerified && not Table->bRejected && Id && Id <= uint32(Table->Actors.Num()) ? Table->Actors[Id - 1].Get() : nullptr;
}

void FRTSNetMapIds::StopWatching()
{
	auto* const World = Cast<UWorld>(M_World.ResolveObjectPtr());
	if (World && M_SpawnHandle.IsValid())
	{
		World->RemoveOnActorSpawnedHandler(M_SpawnHandle);
	}
	M_SpawnHandle.Reset();
	M_NextOrdinal.Empty();
	M_SplineKeys.Empty();
}

void FRTSNetMapIds::NoteSplineChild(AActor* Actor)
{
	const AActor* const Parent = IsValid(Actor) ? Actor->GetOwner() : nullptr;
	if (not IsValid(Parent) || not Parent->IsA<ARTSActorSpline>())
	{
		return;
	}
	auto* const Table = Get(Actor->GetWorld());
	if (not Table || not Table->CanCaptureIdentities() || Table->Count != INDEX_NONE || Table->M_SplineKeys.Contains(FObjectKey(Actor)))
	{
		return;
	}
	const int32 Ordinal = Table->M_NextOrdinal.FindOrAdd(FObjectKey(Parent))++;
	Table->M_SplineKeys.Add(FObjectKey(Actor), RTSNetMapPrivate::Key(*Parent) + TEXT("#") + FString::FromInt(Ordinal));
}

void FRTSNetMapIds::WatchProxy(AActor& Proxy)
{
	// An early load can finish and destroy the proxy before the bootstrap's normal scan.
	UWorld* const World = Proxy.GetWorld();
	if (not FRTSNetHostEvents::Requested(World))
	{
		return;
	}
	auto* const Game = World->GetGameInstance();
	auto* const Bootstrap = Game ? Game->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	if (not Bootstrap)
	{
		return;
	}
	auto& Table = Bootstrap->MapIds;
	Table.Start(*World);
	if (not Table.CanCaptureIdentities() || Table.Count != INDEX_NONE)
	{
		return;
	}
	const FString Name = RTSNetMapPrivate::Key(Proxy) + TEXT("#0");
	if (not Table.M_ProxySlots.Contains(Name))
	{
		Table.M_ProxySlots.Add(Name, 0);
		Table.M_Proxies.Add(&Proxy);
	}
}

void FRTSNetMapIds::Start(UWorld& World)
{
	if (M_World == FObjectKey(&World))
	{
		return;
	}
	StopWatching();
	*this = FRTSNetMapIds();
	M_World = FObjectKey(&World);
	bEventsActive = World.GetNetMode() != NM_Client;
	bM_AwaitingMode = not bEventsActive;
	StartedAt = FPlatformTime::Seconds();
	M_SpawnHandle = World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateStatic(&FRTSNetMapIds::NoteSplineChild));
	for (TActorIterator<ARTSActorProxy> Iterator(&World); Iterator; ++Iterator)
	{
		M_Proxies.Add(*Iterator);
		M_ProxySlots.Add(RTSNetMapPrivate::Key(**Iterator) + TEXT("#0"), 0);
	}
}

void FRTSNetMapIds::NoteProxyChild(const AActor& Proxy, AActor& Child)
{
	auto* const Table = Get(Proxy.GetWorld());
	if (not Table || Table->bM_Frozen || not Table->CanCaptureIdentities())
	{
		return;
	}
	const FString Name = RTSNetMapPrivate::Key(Proxy) + TEXT("#0");
	if (Table->Count == INDEX_NONE)
	{
		Table->M_ProxySlots.FindOrAdd(Name);
		Table->M_ProxyNames.Add(FObjectKey(&Child), Name);
		return;
	}
	const uint32 Id = Table->M_ProxySlots.FindRef(Name);
	if (Id && Table->Actors.IsValidIndex(int32(Id - 1)) && not Table->Actors[Id - 1].IsValid()
		&& RTSNetMapPrivate::Included(Child))
	{
		Table->Actors[Id - 1] = &Child;
		Table->M_Ids.Add(FObjectKey(&Child), Id);
		Table->PollIds.AddUnique(Id);
	}
}

void FRTSNetMapIds::SetClientMode(const bool bEnabled)
{
	bEventsActive = bEnabled;
	bM_AwaitingMode = false;
	if (not bEnabled && not bM_Frozen)
	{
		StopWatching();
		M_Proxies.Reset();
		M_ProxyNames.Reset();
		M_ProxySlots.Reset();
	}
}

void FRTSNetMapIds::Finish(UWorld& World)
{
	if (not bEventsActive || Count != INDEX_NONE || not World.HasBegunPlay())
	{
		return;
	}
	while (not M_Proxies.IsEmpty() && not M_Proxies.Last().IsValid())
	{
		M_Proxies.Pop(EAllowShrinking::No);
	}
	constexpr double ProxyWaitSeconds = 30.;
	if (not M_Proxies.IsEmpty() && FPlatformTime::Seconds() - StartedAt > ProxyWaitSeconds)
	{
		UE_LOG(LogTemp, Warning, TEXT("M2 reserving empty proxy slots after load wait, remaining=%d"), M_Proxies.Num());
		M_Proxies.Reset();
	}
	if (M_Proxies.IsEmpty())
	{
		Build(World);
		StopWatching();
		M_ProxyNames.Empty();
	}
}

uint32 FRTSNetMapIds::SortAndHash(TArray<FString>& Keys)
{
	Keys.Sort([](const FString& Left, const FString& Right)
	{
		return Left.Compare(Right, ESearchCase::CaseSensitive) < 0;
	});
	uint32 Hash = 0;
	for (const FString& Name : Keys)
	{
		Hash = FCrc::MemCrc32(*Name, (Name.Len() + 1) * sizeof(TCHAR), Hash);
	}
	return Hash;
}

void FRTSNetMapIds::Build(UWorld& World)
{
	using namespace RTSNetMapPrivate;
	TMap<FString, AActor*> ByName;
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		AActor& Actor = **Iterator;
		AActor* const Parent = Actor.GetOwner();
		const bool bSpline = IsValid(Parent) && Parent->IsA<ARTSActorSpline>();
		const bool bProxy = Actor.ActorHasTag(FRTSSeededMapRoll::SeededSpawnTag());
		if ((not Actor.IsNetStartupActor() && not bSpline && not bProxy) || not Included(Actor))
		{
			continue;
		}
		FString Name = Key(Actor);
		if (bSpline)
		{
			// A late login may encounter children already present before the spawn delegate was installed.
			NoteSplineChild(&Actor);
			Name = M_SplineKeys.FindRef(FObjectKey(&Actor));
		}
		else if (bProxy)
		{
			Name = M_ProxyNames.FindRef(FObjectKey(&Actor));
			// A locally allocated child name must never enlarge the shared table.
			if (Name.IsEmpty())
			{
				continue;
			}
		}
		if (Name.IsEmpty())
		{
			Name = Key(Actor);
		}
		if (AActor** const Existing = ByName.Find(Name))
		{
			// Give the lexical first actor the bare key irrespective of iterator order.
			AActor* const Other = *Existing;
			if (Key(Actor).Compare(Key(*Other), ESearchCase::CaseSensitive) < 0)
			{
				*Existing = &Actor;
				ByName.Add(Name + TEXT("|") + Key(*Other), Other);
				continue;
			}
			Name += TEXT("|") + Key(Actor);
		}
		ByName.Add(Name, &Actor);
	}
	for (const auto& Reserved : M_ProxySlots)
	{
		if (not ByName.Contains(Reserved.Key))
		{
			ByName.Add(Reserved.Key, nullptr);
		}
	}
	Publish(ByName, World.GetNetMode() != NM_Client);
}

void FRTSNetMapIds::Publish(const TMap<FString, AActor*>& ByName, const bool bHost)
{
	TArray<FString> Keys;
	ByName.GenerateKeyArray(Keys);
	Checksum = SortAndHash(Keys);
	bVerified = bHost;
	Count = Keys.Num();
	for (const FString& Name : Keys)
	{
		AActor* const Actor = ByName.FindChecked(Name);
		const uint32 Id = Actors.Add(Actor) + 1;
		if (uint32* const Slot = M_ProxySlots.Find(Name))
		{
			*Slot = Id;
		}
		if (not Actor)
		{
			continue;
		}
		M_Ids.Add(FObjectKey(Actor), Id);
		if (Actor->IsA<ASupplyPoint>() || Actor->IsA<ACaptureActor>() || Actor->IsA<AScavengeableObject>()
			|| Actor->IsA<AHPActorObjectsMaster>() || Actor->IsA<ASquadController>() || Actor->IsA<ATeamWeapon>())
		{
			PollIds.Add(Id);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("M2 map count=%d checksum=%08x"), Count, Checksum);
}

FString FRTSNetMapIds::Freeze(UWorld& World, const int32 Seed, TArray<FString>& Keys)
{
	using namespace RTSNetMapPrivate;
	Start(World);
	StopWatching();
	bM_Frozen = true;
	bEventsActive = World.GetNetMode() != NM_Client && FRTSNetHostEvents::Requested(&World);
	M_Proxies.Reset();
	M_ProxySlots.Reset();
	TMap<FString, AActor*> ByName;
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		AActor& Actor = **Iterator;
		if (not Actor.IsNetStartupActor())
		{
			continue;
		}
		const auto* const Proxy = Cast<ARTSActorProxy>(&Actor);
		const auto* const Spline = Cast<ARTSActorSpline>(&Actor);
		if (not Proxy && not Spline && not Included(Actor))
		{
			continue;
		}
		const FString Name = Key(Actor);
		if (ByName.Contains(Name) || not FRTSNetWorldRules::GetIsInLevelNamedAlikeOnBothSides(Actor))
		{
			return Name;
		}
		if (not Proxy && not Spline)
		{
			ByName.Add(Name, &Actor);
			continue;
		}
		if (Spline && (not IsValid(Spline->ActorSpline) || not Spline->ActorClassToPlace))
		{
			return Name;
		}
		const int32 Points = Spline ? Spline->ActorSpline->GetNumberOfSplinePoints() : 1;
		UClass* const Child = Proxy ? Proxy->GetActorOptionForNetworkedMatch(Seed).Get() : Spline->ActorClassToPlace.Get();
		if (not Child && Proxy && not Proxy->OptionsToSpawn.IsEmpty())
		{
			return Name;
		}
		if (Proxy)
		{
			M_ProxyPlans.Add(FObjectKey(Proxy), Child ? FSoftObjectPath(Child) : FSoftObjectPath());
		}
		if (not ReserveChildren(ByName, Name, Child, Points))
		{
			return Name;
		}
	}
#if RTS_WITH_MAP_TESTS
	FString Case;
	if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeLive")) && FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Case)
		&& Case == TEXT("OrdersLive"))
	{
		const FString Label(TEXT("NetWindowFixture"));
		M_ProxySlots.Add(Label, 0);
		ByName.Add(Label, nullptr);
	}
#endif
	ByName.GenerateKeyArray(Keys);
	Publish(ByName, World.GetNetMode() != NM_Client);
	return {};
}

bool FRTSNetMapIds::ReserveChildren(TMap<FString, AActor*>& ByName, const FString& Parent, UClass* Child,
                                    const int32 Points)
{
	const AActor* const Default = Child ? Child->GetDefaultObject<AActor>() : nullptr;
	for (int32 Index = 0; Index < Points; ++Index)
	{
		const FString Name = Parent + TEXT("#") + FString::FromInt(Index);
		if (ByName.Contains(Name))
		{
			return false;
		}
		ByName.Add(Name, nullptr);
		M_ProxySlots.Add(Name, 0);
		// Replicated children use their net GUID. The guest never creates a local duplicate.
		if (Default && not Default->GetIsReplicated())
		{
			M_Expected.Add(Name, Child->GetPathName());
		}
	}
	return true;
}

bool FRTSNetMapIds::GetProxyPlan(const AActor& Proxy, FSoftObjectPath& Path)
{
	const auto* const Table = Get(Proxy.GetWorld());
	if (not Table || not Table->bM_Frozen || not Proxy.IsNetStartupActor())
	{
		return false;
	}
	Path = Table->M_ProxyPlans.FindRef(FObjectKey(&Proxy));
	return true;
}

void FRTSNetMapIds::PrepareChild(FActorSpawnParameters& Params, const AActor& Parent, const int32 Ordinal)
{
	auto* const Table = Get(Parent.GetWorld());
	if (not Table || not Table->bM_Frozen || not Parent.IsNetStartupActor())
	{
		return;
	}
	const FString Name = RTSNetMapPrivate::Key(Parent) + TEXT("#") + FString::FromInt(Ordinal);
	Params.CustomPreSpawnInitalization = [Name](AActor* Child)
	{
		auto* const Current = IsValid(Child) ? Get(Child->GetWorld()) : nullptr;
		if (not Current || Child->GetIsReplicated())
		{
			return;
		}
		const uint32 Id = Current->M_ProxySlots.FindRef(Name);
		if (not Id || not Current->Actors.IsValidIndex(int32(Id - 1))
			|| Current->M_Expected.FindRef(Name) != Child->GetClass()->GetPathName())
		{
			Current->bRejected = true;
			return;
		}
		Current->M_Expected.Remove(Name);
		Current->Actors[Id - 1] = Child;
		Current->M_Ids.Add(FObjectKey(Child), Id);
		Current->PollIds.Add(Id);
	};
}
