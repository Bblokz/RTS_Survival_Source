// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokePools.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Resources/RadixitePool/RadixitePoolCrystalsComponent.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokePools, Log, All);

namespace RTSNetSmokePoolsPrivate
{
	using FPool = URadixitePoolCrystalsComponent;
	constexpr double SampleInterval = 2.0;
	constexpr double FirstCut = 5.0;
	constexpr double DestroyAt = 9.0;
	constexpr float RegrowDelay = 3.f;

	struct FDrive
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<FPool> Pool;
		double Started = 0;
		int32 LastSample = INDEX_NONE;
		bool bCut = false;
		bool bDestroyed = false;
	};

	FDrive& GetPoolDrive()
	{
		static FDrive Drive;
		return Drive;
	}

	FPool* SpawnPool(UWorld& World)
	{
		UClass* const Class = LoadClass<AActor>(nullptr,
			TEXT("/Game/RTS_Survival/Blueprints/Environment/RadixitePools/BP_RadixitePool_Siedetopf.BP_RadixitePool_Siedetopf_C"));
		if (not IsValid(Class))
		{
			return nullptr;
		}
		FActorSpawnParameters Parameters;
		Parameters.Name = TEXT("NetSmokeRadixitePool");
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// Above the playspace so the extra crater cannot block another drive.
		const FVector Location(0, 0, 20000);
		AActor* const Actor = World.SpawnActor<AActor>(Class, Location, FRotator::ZeroRotator, Parameters);
		FPool* const Pool = IsValid(Actor) ? Actor->FindComponentByClass<FPool>() : nullptr;
		if (not IsValid(Pool))
		{
			return nullptr;
		}
		auto Settings = Pool->GetRegrowthSettings();
		Settings.RegrowDelaySeconds = RegrowDelay;
		Settings.BlockingRadius = 0;
		Pool->MapTest_SetRegrowthSettings(Settings);
		return Pool;
	}

	void DriveHost(FDrive& Drive, const double Elapsed)
	{
		FPool* const Pool = Drive.Pool.Get();
		ACPPResourceMaster* const Crystal = Pool ? Pool->GetCrystalInSlot(0) : nullptr;
		if (not IsValid(Crystal))
		{
			return;
		}
		if (not Drive.bCut && Elapsed >= FirstCut)
		{
			UResourceComponent* const Resource = Crystal->GetResourceComponent();
			constexpr int32 Half = 2;
			Drive.bCut = IsValid(Resource) && Resource->HarvestResource(Resource->GetTotalAmount() / Half) > 0;
			return;
		}
		if (not Drive.bDestroyed && Elapsed >= DestroyAt)
		{
			Drive.bDestroyed = Crystal->Destroy();
		}
	}

	FString GetCrystalLook(const ACPPResourceMaster* Actor)
	{
		if (not IsValid(Actor))
		{
			return TEXT("gone");
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
		for (const UStaticMeshComponent* const Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->GetFName() == TEXT("Crystal"))
			{
				const FRotator Rotation = Mesh->GetRelativeRotation();
				return FString::Printf(TEXT("%s,%.5f,%.3f,%.3f,%.3f"), *GetNameSafe(Mesh->GetStaticMesh()),
					Mesh->GetRelativeScale3D().X, Rotation.Pitch, Rotation.Yaw, Rotation.Roll);
			}
		}
		return TEXT("unknown");
	}

	void LogSlot(const FPool& Pool, const FString& Key, const int32 Index, const double Time)
	{
		const ACPPResourceMaster* const Actor = Pool.GetCrystalInSlot(Index);
		const UResourceComponent* const Resource = IsValid(Actor) ? Actor->GetResourceComponent() : nullptr;
		const FVector Position = IsValid(Actor) ? Actor->GetActorLocation() : Pool.GetSlotWorldLocation(Index);
		UE_LOG(LogRTSNetSmokePools, Display,
			TEXT("RTS_NET_SMOKE POOL t=%.4f key=%s slot=%d gen=%d x=%.3f y=%.3f z=%.3f scale=%.6f amount=%d look=%s"),
			Time, *Key, Index, Pool.GetRegrowthCount(Index), Position.X, Position.Y, Position.Z,
			IsValid(Actor) ? Actor->GetActorScale3D().X : 0.0, IsValid(Resource) ? Resource->GetTotalAmount() : -1, *GetCrystalLook(Actor));
	}

	void LogPools(UWorld& World, const double Time)
	{
		int32 Count = 0;
		int32 Slots = 0;
		for (TActorIterator<AActor> Actor(&World); Actor; ++Actor)
		{
			const FPool* const Pool = Actor->FindComponentByClass<FPool>();
			if (not IsValid(Pool))
			{
				continue;
			}
			++Count;
			Slots += Pool->GetSlotCount();
			const auto Key = FRTSNetWorldRules::MakeMapActorKey(**Actor);
			const FString Name = Key.LevelPackage + TEXT(":") + Key.ActorName;
			for (int32 Index = 0; Index < Pool->GetSlotCount(); ++Index)
			{
				LogSlot(*Pool, Name, Index, Time);
			}
		}
		UE_LOG(LogRTSNetSmokePools, Display, TEXT("RTS_NET_SMOKE POOLS t=%.4f count=%d slots=%d"), Time, Count, Slots);
	}
}

const AActor* RTSNetSmoke::GetClientDrivePool(const UWorld& World)
{
	const auto& Drive = RTSNetSmokePoolsPrivate::GetPoolDrive();
	if (Drive.World.Get() != &World || not FRTSNetRole::GetIsConnectedClient(&World))
	{
		return nullptr;
	}
	const auto* const Pool = Drive.Pool.Get();
	return IsValid(Pool) ? Pool->GetOwner() : nullptr;
}

void RTSNetSmoke::TickPools(UWorld* World, const bool bHost, const double NowSeconds)
{
	using namespace RTSNetSmokePoolsPrivate;
	if (not FRTSNetRole::GetIsNetworkedMatch(World))
	{
		return;
	}
	FDrive& Drive = GetPoolDrive();
	if (Drive.World.Get() != World)
	{
		Drive = FDrive();
		Drive.World = World;
		Drive.Started = NowSeconds;
		if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDrivePools")))
		{
			Drive.Pool = SpawnPool(*World);
		}
	}
	const double Elapsed = NowSeconds - Drive.Started;
	constexpr double Warmup = 0.5;
	if (Elapsed < Warmup)
	{
		return;
	}
	TActorIterator<ARTSNetStateChannel> Channel(World);
	if (not Channel || (not bHost && not Channel->GetHostClock().GetHasSample()))
	{
		return;
	}
	const double Time = bHost ? NowSeconds - Channel->GetStats().HostClockStartSeconds : Channel->PeekHostTime(NowSeconds);
	const int32 Sample = FMath::FloorToInt(Time / SampleInterval);
	if (Sample != Drive.LastSample)
	{
		Drive.LastSample = Sample;
		LogPools(*World, Time);
		// Make cuts just after a paired snapshot, leaving the full interval for reliable delivery.
		if (bHost && not FRTSNetRole::GetIsConnectedClient(World))
		{
			DriveHost(Drive, Elapsed);
		}
	}
}
#endif
