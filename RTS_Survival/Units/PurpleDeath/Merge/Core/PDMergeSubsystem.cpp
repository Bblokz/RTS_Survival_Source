#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeSubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Engine/World.h"

#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "Engine/DataTable.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"

namespace
{
	bool IsCommandReady(AActor& Actor)
	{
		const ASquadController* Squad = Cast<ASquadController>(&Actor);
		if (IsValid(Squad) && not PDMerge::Core::IsGuest(Actor) && not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			return false;
		}
		ICommands* Commands = Cast<ICommands>(&Actor);
		return Actor.HasActorBegunPlay() && Commands && IsValid(Commands->GetIsValidCommandData());
	}
}

void UPDMergeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	M_SpawnHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(
		this, &UPDMergeSubsystem::OnActorSpawned));
	for (TActorIterator<AActor> Actor(&InWorld); Actor; ++Actor)
	{
		OnActorSpawned(*Actor);
	}
}

void UPDMergeSubsystem::Deinitialize()
{
	bM_ShuttingDown = true;
	if (UWorld* World = GetWorld())
	{
		PDMerge::Net::CleanupReplication(*World);
		World->RemoveOnActorSpawnedHandler(M_SpawnHandle);
		World->GetTimerManager().ClearTimer(M_UpdateTimer);
	}
	M_Pending.Reset();
	M_InitialRosters.Reset();
	M_PermanentUnits.Reset();
	M_Active.Reset();
	M_Retiring.Reset();
	Super::Deinitialize();
}

bool UPDMergeSubsystem::GetSettings(const uint8 Host, FPDMergeSettings& OutSettings)
{
	if (not M_Catalog.IsLoaded() && FPlatformTime::Seconds() >= M_NextLoadAttempt)
	{
		LoadCatalogOnce();
	}
	return M_Catalog.Get(Host, OutSettings);
}

uint32 UPDMergeSubsystem::GetCatalogDigest()
{
	if (bM_ReportedDigest && M_Catalog.IsLoaded())
	{
		return M_Catalog.GetDigest();
	}
	const double Start = FPlatformTime::Seconds();
	const bool bCached = M_Catalog.IsLoaded();
	const double LoadMs = LoadCatalogOnce();
	const uint32 Digest = M_Catalog.GetDigest();
	const double TotalMs = (FPlatformTime::Seconds() - Start) * 1000.;
	if (not bM_ReportedDigest)
	{
		bM_ReportedDigest = true;
		UE_LOG(LogTemp, Display, TEXT("RTS.PDMerge.CatalogDigest world=%s firstMs=%.4f loadObjectMs=%.4f cached=%d digest=%08x"),
			*GetNameSafe(GetWorld()), TotalMs, LoadMs, bCached, Digest);
	}
	return Digest;
}

double UPDMergeSubsystem::LoadCatalogOnce()
{
	if (M_Catalog.IsLoaded())
	{
		return 0.;
	}
	const double Start = FPlatformTime::Seconds();
	UDataTable* const Table = LoadObject<UDataTable>(nullptr, PDMerge::Catalog::AssetPath, nullptr, LOAD_NoWarn);
	const double LoadMs = (FPlatformTime::Seconds() - Start) * 1000.;
	M_Catalog.Load(Table, true);
	if (not M_Catalog.IsLoaded())
	{
		// Avoid synchronous disk retries per unit per frame. A setup digest call always gets a fresh attempt.
		M_NextLoadAttempt = FPlatformTime::Seconds() + 1.;
		UE_LOG(LogTemp, Error, TEXT("PDMerge failed to load %s or its row type. Merge disabled pending retry. Check the cooked table."),
			PDMerge::Catalog::AssetPath);
	}
	return LoadMs;
}

void UPDMergeSubsystem::OnActorSpawned(AActor* Actor)
{
	if (bM_ShuttingDown || not IsValid(Actor) || Actor->IsActorBeingDestroyed() || not PDMerge::Core::IsSupportedClass(*Actor))
	{
		return;
	}
	APDCrawlerSquad* Squad = Cast<APDCrawlerSquad>(Actor);
	if (IsValid(Squad) && PDMerge::Core::HasAuthority(*Squad) && not M_InitialRosters.Contains(FObjectKey(Squad)))
	{
		M_InitialRosters.Add(FObjectKey(Squad));
		Squad->OnEndPlay.AddUniqueDynamic(this, &UPDMergeSubsystem::OnTrackedActorEndPlay);
		if (Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			CaptureInitialRoster(Squad);
		}
		else
		{
			Squad->OnSquadFullyLoaded.AddUObject(this, &UPDMergeSubsystem::CaptureInitialRoster);
		}
	}
	M_Pending.Add(Actor);
	EnsureUpdate();
}

void UPDMergeSubsystem::OnTrackedActorEndPlay(AActor* Actor, EEndPlayReason::Type)
{
	M_InitialRosters.Remove(FObjectKey(Actor));
	M_PermanentUnits.Remove(FObjectKey(Actor));
}

void UPDMergeSubsystem::CaptureInitialRoster(ASquadController* Squad)
{
	using namespace PDMerge::Core;
	if (not IsValid(Squad) || not HasAuthority(*Squad) || not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return;
	}
	FInitialCrawlerRoster* Roster = M_InitialRosters.Find(FObjectKey(Squad));
	if (Roster == nullptr)
	{
		return;
	}
	TArray<FObjectKey> Members;
	for (const ASquadUnit* Member : Squad->GetSquadUnitsForNetRoster())
	{
		if (IsValid(Member) && not Member->IsActorBeingDestroyed() && Member->IsA<APDCrawler>()
			&& not Member->GetIsHostDrivenPuppet() && HasAuthority(*Member))
		{
			Members.Emplace(Member);
		}
	}
	Roster->Capture(true, MoveTemp(Members));
	if (HasPermanentOrigin(*Squad))
	{
		MarkInitialRoster(*Squad, *Roster);
	}
}

void UPDMergeSubsystem::MarkInitialRoster(ASquadController& Squad, PDMerge::Core::FInitialCrawlerRoster& Roster)
{
	TArray<FObjectKey> Present;
	for (const ASquadUnit* Member : Squad.GetSquadUnitsForNetRoster())
	{
		if (IsValid(Member) && not Member->IsActorBeingDestroyed() && PDMerge::Core::HasAuthority(*Member)
			&& not Member->GetIsHostDrivenPuppet())
		{
			Present.Emplace(Member);
		}
	}
	const TArray<FObjectKey> InitialMembers = Roster.TakeMembers(Present);
	for (const FObjectKey Key : InitialMembers)
	{
		if (AActor* Member = Cast<AActor>(Key.ResolveObjectPtr()); IsValid(Member))
		{
			M_PermanentUnits.Add(Key);
			Member->OnEndPlay.AddUniqueDynamic(this, &UPDMergeSubsystem::OnTrackedActorEndPlay);
		}
	}
	if (not InitialMembers.IsEmpty() && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		PDMerge::Net::SourceChanged(Squad);
	}
}

bool UPDMergeSubsystem::HasPermanentOrigin(const AActor& Unit) const
{
	return M_PermanentUnits.Contains(FObjectKey(&Unit));
}

void UPDMergeSubsystem::MarkPermanent(AActor& Unit)
{
	using namespace PDMerge::Core;
	if (bM_ShuttingDown || HasPermanentOrigin(Unit))
	{
		return;
	}
	M_PermanentUnits.Add(FObjectKey(&Unit));
	Unit.OnEndPlay.AddUniqueDynamic(this, &UPDMergeSubsystem::OnTrackedActorEndPlay);
	if (ASquadController* Squad = Cast<ASquadController>(&Unit))
	{
		if (FInitialCrawlerRoster* Roster = M_InitialRosters.Find(FObjectKey(Squad)))
		{
			MarkInitialRoster(*Squad, *Roster);
		}
		else if (not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			OnActorSpawned(Squad);
		}
	}
	if (UPDMergeComponent* State = Component(Unit); IsValid(State))
	{
		State->OnRosterChanged();
		return;
	}
	M_Pending.Add(&Unit);
	EnsureUpdate();
}

void UPDMergeSubsystem::EnsureUpdate()
{
	constexpr float RegistrationAndRefreshSeconds = 0.1f;
	if (not bM_ShuttingDown && not GetWorld()->GetTimerManager().IsTimerActive(M_UpdateTimer))
	{
		GetWorld()->GetTimerManager().SetTimer(M_UpdateTimer, this, &UPDMergeSubsystem::Update,
			RegistrationAndRefreshSeconds, true);
	}
}

void UPDMergeSubsystem::TryRegister(const TWeakObjectPtr<AActor>& WeakActor)
{
	using namespace PDMerge;
	AActor* Actor = WeakActor.Get();
	if (not IsValid(Actor) || Actor->IsActorBeingDestroyed())
	{
		M_Pending.Remove(WeakActor);
		return;
	}
	const uint8 Pick = Core::Pick(*Actor);
	if (Pick == 0 || not FRTSPlayers::IsValidPlayer(Core::Owner(*Actor)) || not IsCommandReady(*Actor))
	{
		return;
	}
	M_Pending.Remove(WeakActor);
	FPDMergeSettings Settings;
	const bool bEnabled = Pick == Crawler
		? GetSettings(Ram, Settings) || GetSettings(QuillWalker, Settings)
		: GetSettings(Pick, Settings);
	if (bEnabled && not IsValid(Core::Component(*Actor)))
	{
		UPDMergeComponent* State = NewObject<UPDMergeComponent>(Actor);
		Actor->AddInstanceComponent(State);
		State->RegisterComponent();
		State->Install(Pick, Settings);
	}
}

void UPDMergeSubsystem::Update()
{
	const TArray<TWeakObjectPtr<AActor>> Pending = M_Pending.Array();
	for (const TWeakObjectPtr<AActor>& WeakActor : Pending)
	{
		TryRegister(WeakActor);
	}
	const TArray<TWeakObjectPtr<UPDMergeComponent>> Active = M_Active.Array();
	for (const TWeakObjectPtr<UPDMergeComponent>& WeakHost : Active)
	{
		UPDMergeComponent* Host = WeakHost.Get();
		if (not IsValid(Host) || not Host->Update())
		{
			M_Active.Remove(WeakHost);
		}
	}
	if (M_Pending.IsEmpty() && M_Active.IsEmpty())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_UpdateTimer);
	}
}

UPDMergeComponent* UPDMergeSubsystem::FindIntake(const ASquadController& Source, const uint64 Serial) const
{
	for (const TWeakObjectPtr<UPDMergeComponent>& WeakHost : M_Active)
	{
		UPDMergeComponent* Host = WeakHost.Get();
		if (IsValid(Host) && Host->HasLease(Source, Serial))
		{
			return Host;
		}
	}
	return nullptr;
}

void UPDMergeSubsystem::Activate(UPDMergeComponent& Host)
{
	if (not bM_ShuttingDown)
	{
		M_Active.Add(&Host);
		EnsureUpdate();
	}
}

void UPDMergeSubsystem::Remove(UPDMergeComponent& Host)
{
	M_Active.Remove(&Host);
}

bool UPDMergeSubsystem::IsRetiring(const ASquadUnit& Member) const
{
	return M_Retiring.Contains(FObjectKey(&Member));
}

void UPDMergeSubsystem::MarkRetiring(ASquadUnit& Member)
{
	M_Retiring.Add(FObjectKey(&Member));
}

void UPDMergeSubsystem::ClearRetiring(const FObjectKey Member)
{
	M_Retiring.Remove(Member);
}

